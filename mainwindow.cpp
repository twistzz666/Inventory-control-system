#include "mainwindow.h"
#include "databasemanager.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlRelationalDelegate>
#include <QSqlRelationalTableModel>
#include <QSqlTableModel>
#include <QStackedWidget>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif
#include <QTableView>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

// ─────────────────────────────────────────────────────────────────────────────
static constexpr int SIDEBAR_W   = 220;
static constexpr int ANIM_MS     = 220;

static const char *SQL_MOVEMENTS =
    "SELECT "
    "CASE WHEN kind='INCOME' THEN '↓ Приход' ELSE '↑ Расход' END AS \"Тип\","
    "product_name AS \"Товар\","
    "quantity     AS \"Кол-во\","
    "details      AS \"Источник/Назначение\","
    "TO_CHAR(created_at,'DD.MM.YYYY HH24:MI') AS \"Дата\" "
    "FROM ("
    "  SELECT io.created_at,'INCOME' AS kind,p.name AS product_name,"
    "         ioi.quantity,COALESCE(s.name,'—') AS details "
    "  FROM income_order_items ioi "
    "  JOIN income_orders io ON io.id=ioi.order_id "
    "  JOIN products p ON p.id=ioi.product_id "
    "  LEFT JOIN suppliers s ON s.id=io.supplier_id "
    "  UNION ALL "
    "  SELECT eo.created_at,'EXPENSE',p.name,eoi.quantity,eo.destination "
    "  FROM expense_order_items eoi "
    "  JOIN expense_orders eo ON eo.id=eoi.order_id "
    "  JOIN products p ON p.id=eoi.product_id "
    ") mv ORDER BY created_at DESC LIMIT 20";

static const char *SQL_LOW_STOCK =
    "SELECT p.name AS \"Товар\",p.quantity AS \"На складе\","
    "p.min_quantity AS \"Минимум\","
    "(p.min_quantity-p.quantity) AS \"Дефицит\","
    "p.unit AS \"Ед.\" "
    "FROM products p WHERE p.quantity < p.min_quantity "
    "ORDER BY 4 DESC";

static const char *SQL_INCOME_HIST =
    "SELECT TO_CHAR(io.created_at,'DD.MM.YYYY HH24:MI') AS \"Дата\","
    "p.name AS \"Товар\",ioi.quantity AS \"Кол-во\","
    "ioi.unit_price AS \"Цена за ед.\","
    "COALESCE(s.name,'—') AS \"Поставщик\","
    "io.note AS \"Примечание\" "
    "FROM income_order_items ioi "
    "JOIN income_orders io ON io.id=ioi.order_id "
    "JOIN products p ON p.id=ioi.product_id "
    "LEFT JOIN suppliers s ON s.id=io.supplier_id "
    "ORDER BY io.created_at DESC LIMIT 50";

static const char *SQL_EXPENSE_HIST =
    "SELECT TO_CHAR(eo.created_at,'DD.MM.YYYY HH24:MI') AS \"Дата\","
    "p.name AS \"Товар\",eoi.quantity AS \"Кол-во\","
    "eo.destination AS \"Назначение\","
    "eo.note AS \"Примечание\" "
    "FROM expense_order_items eoi "
    "JOIN expense_orders eo ON eo.id=eoi.order_id "
    "JOIN products p ON p.id=eoi.product_id "
    "ORDER BY eo.created_at DESC LIMIT 50";

// ─────────────────────────────────────────────────────────────────────────────
// Constructor / Destructor
// ─────────────────────────────────────────────────────────────────────────────
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("Складской менеджер");
    resize(1280, 820);
    setMinimumSize(960, 620);

    qApp->setStyleSheet(buildStyleSheet());

    DatabaseManager db;
    if (!db.initialize()) {
        QMessageBox::critical(this, "Ошибка базы данных",
            "Не удалось подключиться к PostgreSQL.\n"
            "Проверьте Docker-контейнер и переменные окружения.\n\n"
            "Подробности: " + db.lastError());
        return;
    }

    setupAppUi();
    refreshAll();
    navigateTo(0);
}

MainWindow::~MainWindow()
{
    delete ui;
}

// ─────────────────────────────────────────────────────────────────────────────
// Stylesheet (amber / dark-charcoal)
// ─────────────────────────────────────────────────────────────────────────────
QString MainWindow::buildStyleSheet() const
{
    return R"(
QMainWindow, QWidget {
    background-color: #1C1917;
    color: #D6D3D1;
    font-size: 13px;
}
/* ── Header ── */
QFrame#headerBar {
    background-color: #0C0A09;
    border-bottom: 2px solid #292524;
    min-height: 54px;
    max-height: 54px;
}
QPushButton#hamburger {
    background: transparent;
    color: #A8A29E;
    border: none;
    font-size: 22px;
    padding: 0 10px;
    min-width: 46px; max-width: 46px;
    min-height: 46px; max-height: 46px;
    border-radius: 8px;
}
QPushButton#hamburger:hover { background-color: #292524; color: #FEF3C7; }
QLabel#appTitle {
    color: #FEF3C7;
    font-size: 17px;
    font-weight: bold;
    background: transparent;
    letter-spacing: 0.5px;
}
QLabel#connStatus {
    color: #D97706;
    font-size: 12px;
    background: transparent;
}
/* ── Sidebar ── */
QFrame#sidebar {
    background-color: #0C0A09;
    border-right: 1px solid #292524;
}
QLabel#sideHeader {
    color: #D97706;
    font-size: 13px;
    font-weight: bold;
    background: transparent;
    padding: 16px 20px 8px 20px;
    letter-spacing: 1px;
}
QPushButton#navBtn {
    background: transparent;
    color: #78716C;
    border: none;
    border-radius: 0;
    text-align: left;
    padding: 11px 20px;
    font-size: 14px;
    min-height: 44px;
}
QPushButton#navBtn:hover { background-color: #1C1917; color: #D6D3D1; }
QPushButton#navBtn:checked {
    background-color: #1C1917;
    color: #D97706;
    border-left: 3px solid #D97706;
    padding-left: 17px;
    font-weight: bold;
}
QLabel#sideFooter {
    color: #44403C;
    font-size: 11px;
    background: transparent;
    padding: 10px 20px;
}
/* ── Page titles ── */
QLabel#pageTitle {
    color: #FEF3C7;
    font-size: 22px;
    font-weight: bold;
    background: transparent;
}
QLabel#sectionTitle {
    color: #A8A29E;
    font-size: 12px;
    font-weight: bold;
    background: transparent;
    letter-spacing: 1px;
}
/* ── Stat cards ── */
QFrame#statCard {
    background-color: #292524;
    border: 1px solid #3C3836;
    border-radius: 12px;
}
QLabel#statTitle {
    color: #78716C;
    font-size: 11px;
    font-weight: bold;
    background: transparent;
    letter-spacing: 1px;
}
QLabel#statValue {
    font-size: 34px;
    font-weight: bold;
    background: transparent;
}
/* ── Buttons ── */
QPushButton {
    background-color: #292524;
    color: #D6D3D1;
    border: 1px solid #44403C;
    border-radius: 7px;
    padding: 7px 16px;
    min-height: 32px;
}
QPushButton:hover { background-color: #3C3836; border-color: #78716C; }
QPushButton:pressed { background-color: #1C1917; }
QPushButton#primaryBtn {
    background-color: #D97706;
    color: #1C1917;
    border: none;
    font-weight: bold;
    border-radius: 7px;
}
QPushButton#primaryBtn:hover { background-color: #F59E0B; }
QPushButton#primaryBtn:pressed { background-color: #B45309; }
QPushButton#dangerBtn {
    background-color: #2A0F0F;
    color: #FCA5A5;
    border: 1px solid #7F1D1D;
    border-radius: 7px;
}
QPushButton#dangerBtn:hover { background-color: #3C1515; border-color: #991B1B; }
QPushButton#filterBtn {
    background-color: #292524;
    color: #A8A29E;
    border: 1px solid #44403C;
    border-radius: 7px;
    padding: 7px 18px;
}
QPushButton#filterBtn:checked {
    background-color: #D97706;
    color: #1C1917;
    border-color: #D97706;
    font-weight: bold;
}
QPushButton#filterBtn:hover:!checked { background-color: #3C3836; }
/* ── Tables ── */
QTableView {
    background-color: #1C1917;
    alternate-background-color: #222120;
    color: #D6D3D1;
    gridline-color: #292524;
    border: 1px solid #292524;
    border-radius: 8px;
    selection-background-color: #44403C;
    selection-color: #FEF3C7;
}
QTableView::item { padding: 5px 8px; }
QHeaderView::section {
    background-color: #0C0A09;
    color: #D97706;
    padding: 8px 10px;
    border: none;
    border-bottom: 1px solid #44403C;
    border-right: 1px solid #1C1917;
    font-weight: bold;
    font-size: 12px;
}
QHeaderView::section:last { border-right: none; }
QTableCornerButton::section { background-color: #0C0A09; border: none; }
/* ── Inputs ── */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background-color: #292524;
    color: #D6D3D1;
    border: 1px solid #44403C;
    border-radius: 7px;
    padding: 7px 10px;
    min-height: 32px;
    selection-background-color: #D97706;
    selection-color: #1C1917;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #D97706;
}
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover {
    border-color: #57534E;
}
QComboBox::drop-down { border: none; width: 24px; }
QComboBox QAbstractItemView {
    background-color: #292524;
    color: #D6D3D1;
    border: 1px solid #44403C;
    selection-background-color: #44403C;
    selection-color: #FEF3C7;
    outline: none;
}
QSpinBox::up-button, QSpinBox::down-button,
QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
    background-color: #3C3836;
    border: none;
    border-radius: 3px;
    width: 18px;
}
QSpinBox::up-button:hover, QSpinBox::down-button:hover,
QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover {
    background-color: #57534E;
}
/* ── GroupBox ── */
QGroupBox {
    border: 1px solid #44403C;
    border-radius: 10px;
    margin-top: 16px;
    padding-top: 8px;
    color: #78716C;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 14px;
    padding: 2px 8px;
    color: #D97706;
    font-weight: bold;
    font-size: 13px;
}
/* ── Scrollbars ── */
QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background: #3C3836;
    border-radius: 4px;
    min-height: 20px;
}
QScrollBar::handle:vertical:hover { background: #57534E; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar:horizontal {
    background: transparent;
    height: 8px;
}
QScrollBar::handle:horizontal {
    background: #3C3836;
    border-radius: 4px;
}
/* ── Status bar ── */
QStatusBar {
    background-color: #0C0A09;
    color: #57534E;
    border-top: 1px solid #292524;
    font-size: 12px;
}
/* ── Dialogs ── */
QDialog { background-color: #1C1917; }
QMessageBox { background-color: #292524; }
QMessageBox QLabel { color: #D6D3D1; background: transparent; }
QDialogButtonBox QPushButton { min-width: 88px; }
)";
}

// ─────────────────────────────────────────────────────────────────────────────
// Main UI construction
// ─────────────────────────────────────────────────────────────────────────────
void MainWindow::setupAppUi()
{
    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *root = new QVBoxLayout(central);
    root->setSpacing(0);
    root->setContentsMargins(0, 0, 0, 0);

    // ── Header ─────────────────────────────────────────────────────────
    auto *header = new QFrame(central);
    header->setObjectName("headerBar");
    auto *hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(10, 0, 20, 0);
    hLay->setSpacing(10);

    auto *hamburger = new QPushButton("☰", header);
    hamburger->setObjectName("hamburger");
    hamburger->setFlat(true);

    auto *appTitle = new QLabel("Складской менеджер", header);
    appTitle->setObjectName("appTitle");

    auto *connLbl = new QLabel("●  Подключено к PostgreSQL", header);
    connLbl->setObjectName("connStatus");

    hLay->addWidget(hamburger);
    hLay->addWidget(appTitle);
    hLay->addStretch();
    hLay->addWidget(connLbl);

    // ── Content row ─────────────────────────────────────────────────────
    auto *contentWidget = new QWidget(central);
    auto *cLay = new QHBoxLayout(contentWidget);
    cLay->setSpacing(0);
    cLay->setContentsMargins(0, 0, 0, 0);

    // ── Sidebar ─────────────────────────────────────────────────────────
    m_sidebar = new QFrame(contentWidget);
    m_sidebar->setObjectName("sidebar");
    m_sidebar->setMinimumWidth(0);
    m_sidebar->setMaximumWidth(SIDEBAR_W);
    m_sidebar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    auto *sLay = new QVBoxLayout(m_sidebar);
    sLay->setContentsMargins(0, 0, 0, 0);
    sLay->setSpacing(0);

    auto *sideHdr = new QLabel("СКЛАД", m_sidebar);
    sideHdr->setObjectName("sideHeader");
    sLay->addWidget(sideHdr);

    // Nav items
    struct Nav { QString icon; QString label; };
    const QList<Nav> navItems = {
        {"  🏠", "  Главная"},
        {"  📦", "  Товары"},
        {"  🏷", "  Категории"},
        {"  🚚", "  Поставщики"},
        {"  ↓", "  Приход"},
        {"  ↑", "  Расход"},
        {"  📊", "  Отчёты"},
        {"  👥", "  Сотрудники"},
        {"  📝", "  Журнал операций"},
        {"  🗄", "  Схема БД"},
    };

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);
    for (int i = 0; i < navItems.size(); ++i) {
        auto *btn = new QPushButton(navItems[i].icon + navItems[i].label, m_sidebar);
        btn->setObjectName("navBtn");
        btn->setCheckable(true);
        btn->setFlat(true);
        btn->setMinimumHeight(44);
        sLay->addWidget(btn);
        m_navGroup->addButton(btn, i);
    }

    sLay->addStretch();
    auto *sideFooter = new QLabel("v1.0  •  Qt + PostgreSQL", m_sidebar);
    sideFooter->setObjectName("sideFooter");
    sLay->addWidget(sideFooter);

    // ── Models (created before pages so pages can use them) ─────────────
    m_categoriesModel = new QSqlTableModel(this);
    m_categoriesModel->setTable("categories");
    m_categoriesModel->setEditStrategy(QSqlTableModel::OnFieldChange);

    m_suppliersModel = new QSqlTableModel(this);
    m_suppliersModel->setTable("suppliers");
    m_suppliersModel->setEditStrategy(QSqlTableModel::OnFieldChange);

    m_productsModel = new QSqlRelationalTableModel(this);
    m_productsModel->setTable("products");
    m_productsModel->setRelation(2, QSqlRelation("categories", "id", "name"));
    m_productsModel->setEditStrategy(QSqlTableModel::OnFieldChange);

    m_employeesModel = new QSqlTableModel(this);
    m_employeesModel->setTable("employees");
    m_employeesModel->setEditStrategy(QSqlTableModel::OnFieldChange);

    m_reportModel    = new QSqlQueryModel(this);
    m_dashMovModel   = new QSqlQueryModel(this);
    m_dashAlertModel = new QSqlQueryModel(this);
    m_incomeHistModel = new QSqlQueryModel(this);
    m_expHistModel    = new QSqlQueryModel(this);
    m_auditModel      = new QSqlQueryModel(this);

    // ── Stacked pages ───────────────────────────────────────────────────
    m_stack = new QStackedWidget(contentWidget);
    m_stack->addWidget(buildDashboardPage());  // 0
    m_stack->addWidget(buildProductsPage());   // 1
    m_stack->addWidget(buildCategoriesPage()); // 2
    m_stack->addWidget(buildSuppliersPage());  // 3
    m_stack->addWidget(buildIncomePage());     // 4
    m_stack->addWidget(buildExpensePage());    // 5
    m_stack->addWidget(buildReportsPage());    // 6
    m_stack->addWidget(buildEmployeesPage());  // 7
    m_stack->addWidget(buildAuditPage());      // 8
    m_stack->addWidget(buildSchemaPage());     // 9

    cLay->addWidget(m_sidebar);
    cLay->addWidget(m_stack, 1);

    root->addWidget(header);
    root->addWidget(contentWidget, 1);

    // ── Sidebar animation ───────────────────────────────────────────────
    m_sideAnim = new QPropertyAnimation(m_sidebar, "maximumWidth", this);
    m_sideAnim->setDuration(ANIM_MS);
    m_sideAnim->setEasingCurve(QEasingCurve::OutCubic);

    connect(hamburger, &QPushButton::clicked, this, &MainWindow::toggleSidebar);
    connect(m_navGroup, &QButtonGroup::idClicked, this, &MainWindow::navigateTo);
    connect(m_productsModel, &QSqlTableModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &) {
        writeAuditLog("UPDATE", "products", -1, "Изменены данные товара.");
    });
    connect(m_categoriesModel, &QSqlTableModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &) {
        writeAuditLog("UPDATE", "categories", -1, "Изменены данные категории.");
    });
    connect(m_suppliersModel, &QSqlTableModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &) {
        writeAuditLog("UPDATE", "suppliers", -1, "Изменены данные поставщика.");
    });
    connect(m_employeesModel, &QSqlTableModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &) {
        writeAuditLog("UPDATE", "employees", -1, "Изменены данные сотрудника.");
    });

    statusBar()->showMessage("Готово  •  Складской менеджер v1.0");
}

// ─────────────────────────────────────────────────────────────────────────────
// Stat card helper
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildStatCard(const QString &title, QLabel *&outValue, const QString &color)
{
    auto *card = new QFrame();
    card->setObjectName("statCard");
    card->setMinimumHeight(110);
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(20, 16, 20, 16);
    lay->setSpacing(4);

    auto *tLbl = new QLabel(title.toUpper(), card);
    tLbl->setObjectName("statTitle");

    outValue = new QLabel("—", card);
    outValue->setObjectName("statValue");
    outValue->setStyleSheet(QString("color:%1;").arg(color));

    lay->addWidget(tLbl);
    lay->addWidget(outValue);
    lay->addStretch();
    return card;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Dashboard
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildDashboardPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(20);

    auto *titleLbl = new QLabel("Главная", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    // Stat cards
    auto *cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(16);
    cardsRow->addWidget(buildStatCard("Всего товаров",  m_statProducts,  "#D97706"));
    cardsRow->addWidget(buildStatCard("Мало на складе", m_statLowStock,  "#FB923C"));
    cardsRow->addWidget(buildStatCard("Приходов сегодня",  m_statIncomeDay, "#A78BFA"));
    cardsRow->addWidget(buildStatCard("Расходов сегодня",  m_statExpDay,    "#F472B6"));
    lay->addLayout(cardsRow);

    // Recent movements
    auto *movGroup = new QGroupBox("Последние движения", page);
    auto *movLay = new QVBoxLayout(movGroup);
    movLay->setContentsMargins(12, 8, 12, 12);

    auto *movView = new QTableView(movGroup);
    movView->setModel(m_dashMovModel);
    movView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    movView->setAlternatingRowColors(true);
    movView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    movView->verticalHeader()->setVisible(false);
    movView->setSelectionBehavior(QAbstractItemView::SelectRows);
    movView->setMaximumHeight(220);
    movLay->addWidget(movView);
    lay->addWidget(movGroup);

    // Low stock alert
    auto *alertGroup = new QGroupBox("⚠️  Критически низкий запас", page);
    alertGroup->setStyleSheet("QGroupBox{border-color:#7C2D12;}"
                              "QGroupBox::title{color:#FB923C;}");
    auto *alertLay = new QVBoxLayout(alertGroup);
    alertLay->setContentsMargins(12, 8, 12, 12);

    auto *alertView = new QTableView(alertGroup);
    alertView->setModel(m_dashAlertModel);
    alertView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    alertView->setAlternatingRowColors(true);
    alertView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    alertView->verticalHeader()->setVisible(false);
    alertView->setMaximumHeight(180);
    alertLay->addWidget(alertView);
    lay->addWidget(alertGroup);

    lay->addStretch();
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Products
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildProductsPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Товары", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    // Search
    auto *searchEdit = new QLineEdit(page);
    searchEdit->setPlaceholderText("🔍  Поиск по названию...");
    searchEdit->setMaximumWidth(340);

    auto *tableView = new QTableView(page);
    tableView->setModel(m_productsModel);
    tableView->setItemDelegate(new QSqlRelationalDelegate(tableView));
    tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableView->setAlternatingRowColors(true);
    tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView->verticalHeader()->setVisible(false);

    // Buttons
    auto *btnRow = new QHBoxLayout();
    auto *addBtn = new QPushButton("+ Добавить", page);
    addBtn->setObjectName("primaryBtn");
    auto *delBtn = new QPushButton("Удалить", page);
    delBtn->setObjectName("dangerBtn");
    auto *saveBtn = new QPushButton("✓  Сохранить", page);
    auto *refreshBtn = new QPushButton("↻  Обновить", page);

    connect(addBtn, &QPushButton::clicked, this, [this, tableView]() {
        m_productsModel->insertRow(0);
        writeAuditLog("CREATE", "products", -1, "Создана новая строка товара (черновик).");
        tableView->scrollToTop();
        tableView->setCurrentIndex(m_productsModel->index(0, 1));
        tableView->edit(m_productsModel->index(0, 1));
    });
    connect(delBtn, &QPushButton::clicked, this, [this, tableView]() {
        const auto idx = tableView->currentIndex();
        if (!idx.isValid()) {
            QMessageBox::information(this, "Выбор", "Выберите товар для удаления.");
            return;
        }
        const QString name = m_productsModel->data(m_productsModel->index(idx.row(), 1)).toString();
        if (QMessageBox::question(this, "Подтверждение",
                QString("Удалить товар «%1»?").arg(name),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            const int productId = m_productsModel->data(m_productsModel->index(idx.row(), 0)).toInt();
            m_productsModel->removeRow(idx.row());
            m_productsModel->submitAll();
            refreshProductCombos();
            writeAuditLog("DELETE", "products", productId, QString("Удалён товар: %1").arg(name));
        }
    });
    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        if (!m_productsModel->submitAll())
            QMessageBox::warning(this, "Ошибка", m_productsModel->lastError().text());
        else {
            refreshProductCombos();
            writeAuditLog("UPDATE", "products", -1, "Сохранены изменения в таблице товаров.");
        }
    });
    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        refreshReferenceModels();
    });
    connect(searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_productsModel->setFilter(t.isEmpty() ? QString()
            : QString("products.name ILIKE '%%%1%%'").arg(t));
    });

    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addWidget(saveBtn);
    btnRow->addStretch();
    btnRow->addWidget(refreshBtn);

    lay->addWidget(searchEdit);
    lay->addWidget(tableView, 1);
    lay->addLayout(btnRow);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Categories
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildCategoriesPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Категории", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    auto *searchEdit = new QLineEdit(page);
    searchEdit->setPlaceholderText("🔍  Поиск...");
    searchEdit->setMaximumWidth(300);

    auto *tableView = new QTableView(page);
    tableView->setModel(m_categoriesModel);
    tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableView->setAlternatingRowColors(true);
    tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView->verticalHeader()->setVisible(false);

    auto *btnRow = new QHBoxLayout();
    auto *addBtn = new QPushButton("+ Добавить", page);
    addBtn->setObjectName("primaryBtn");
    auto *delBtn = new QPushButton("Удалить", page);
    delBtn->setObjectName("dangerBtn");
    auto *refreshBtn = new QPushButton("↻  Обновить", page);

    connect(addBtn, &QPushButton::clicked, this, [this, tableView]() {
        m_categoriesModel->insertRow(0);
        writeAuditLog("CREATE", "categories", -1, "Создана новая строка категории (черновик).");
        tableView->scrollToTop();
        tableView->setCurrentIndex(m_categoriesModel->index(0, 1));
        tableView->edit(m_categoriesModel->index(0, 1));
    });
    connect(delBtn, &QPushButton::clicked, this, [this, tableView]() {
        const auto idx = tableView->currentIndex();
        if (!idx.isValid()) {
            QMessageBox::information(this, "Выбор", "Выберите строку для удаления.");
            return;
        }
        const QString name = m_categoriesModel->data(m_categoriesModel->index(idx.row(), 1)).toString();
        if (QMessageBox::question(this, "Подтверждение",
                QString("Удалить категорию «%1»?").arg(name),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            const int categoryId = m_categoriesModel->data(m_categoriesModel->index(idx.row(), 0)).toInt();
            m_categoriesModel->removeRow(idx.row());
            m_categoriesModel->submitAll();
            refreshReferenceModels();
            writeAuditLog("DELETE", "categories", categoryId, QString("Удалена категория: %1").arg(name));
        }
    });
    connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshReferenceModels(); });
    connect(searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_categoriesModel->setFilter(t.isEmpty() ? QString()
            : QString("name ILIKE '%%%1%%'").arg(t));
    });

    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addStretch();
    btnRow->addWidget(refreshBtn);

    lay->addWidget(searchEdit);
    lay->addWidget(tableView, 1);
    lay->addLayout(btnRow);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Suppliers
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildSuppliersPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Поставщики", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    auto *searchEdit = new QLineEdit(page);
    searchEdit->setPlaceholderText("🔍  Поиск...");
    searchEdit->setMaximumWidth(340);

    auto *tableView = new QTableView(page);
    tableView->setModel(m_suppliersModel);
    tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableView->setAlternatingRowColors(true);
    tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView->verticalHeader()->setVisible(false);

    auto *btnRow = new QHBoxLayout();
    auto *addBtn = new QPushButton("+ Добавить", page);
    addBtn->setObjectName("primaryBtn");
    auto *delBtn = new QPushButton("Удалить", page);
    delBtn->setObjectName("dangerBtn");
    auto *refreshBtn = new QPushButton("↻  Обновить", page);

    connect(addBtn, &QPushButton::clicked, this, [this, tableView]() {
        m_suppliersModel->insertRow(0);
        writeAuditLog("CREATE", "suppliers", -1, "Создана новая строка поставщика (черновик).");
        tableView->scrollToTop();
        tableView->setCurrentIndex(m_suppliersModel->index(0, 1));
        tableView->edit(m_suppliersModel->index(0, 1));
    });
    connect(delBtn, &QPushButton::clicked, this, [this, tableView]() {
        const auto idx = tableView->currentIndex();
        if (!idx.isValid()) {
            QMessageBox::information(this, "Выбор", "Выберите строку.");
            return;
        }
        const QString name = m_suppliersModel->data(m_suppliersModel->index(idx.row(), 1)).toString();
        if (QMessageBox::question(this, "Подтверждение",
                QString("Удалить поставщика «%1»?").arg(name),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            const int supplierId = m_suppliersModel->data(m_suppliersModel->index(idx.row(), 0)).toInt();
            m_suppliersModel->removeRow(idx.row());
            m_suppliersModel->submitAll();
            writeAuditLog("DELETE", "suppliers", supplierId, QString("Удалён поставщик: %1").arg(name));
        }
    });
    connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshReferenceModels(); });
    connect(searchEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_suppliersModel->setFilter(t.isEmpty() ? QString()
            : QString("name ILIKE '%%%1%%'").arg(t));
    });

    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addStretch();
    btnRow->addWidget(refreshBtn);

    lay->addWidget(searchEdit);
    lay->addWidget(tableView, 1);
    lay->addLayout(btnRow);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Income
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildIncomePage()
{
    auto *page = new QWidget();
    auto *lay  = new QHBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(24);

    // ── Left: form ──────────────────────────────────────────────────────
    auto *formWidget = new QWidget(page);
    formWidget->setFixedWidth(360);
    auto *fLay = new QVBoxLayout(formWidget);
    fLay->setContentsMargins(0, 0, 0, 0);
    fLay->setSpacing(12);

    auto *titleLbl = new QLabel("Операция прихода", formWidget);
    titleLbl->setObjectName("pageTitle");
    fLay->addWidget(titleLbl);

    auto *formGroup = new QGroupBox("Новая поставка", formWidget);
    auto *form = new QFormLayout(formGroup);
    form->setSpacing(10);
    form->setContentsMargins(16, 12, 16, 16);
    form->setLabelAlignment(Qt::AlignRight);

    m_incomeProduct  = new QComboBox(formGroup);
    m_incomeSupplier = new QComboBox(formGroup);
    m_incomeQty      = new QSpinBox(formGroup);
    m_incomePrice    = new QDoubleSpinBox(formGroup);
    m_incomeNote     = new QLineEdit(formGroup);

    m_incomeQty->setRange(1, 1000000);
    m_incomePrice->setRange(0, 100000000);
    m_incomePrice->setDecimals(2);
    m_incomePrice->setSuffix(" ₽");
    m_incomeNote->setPlaceholderText("Необязательно");

    form->addRow("Товар:", m_incomeProduct);
    form->addRow("Поставщик:", m_incomeSupplier);
    form->addRow("Количество:", m_incomeQty);
    form->addRow("Цена за ед.:", m_incomePrice);
    form->addRow("Примечание:", m_incomeNote);

    auto *confirmBtn = new QPushButton("✓  Провести приход", formGroup);
    confirmBtn->setObjectName("primaryBtn");
    confirmBtn->setMinimumHeight(40);
    form->addRow("", confirmBtn);

    connect(confirmBtn, &QPushButton::clicked, this, [this]() {
        if (runMovementTransaction(true)) {
            m_incomeQty->setValue(1);
            m_incomePrice->setValue(0);
            m_incomeNote->clear();
            QMessageBox::information(this, "Готово", "Приход зарегистрирован.");
            writeAuditLog("INCOME", "income_orders", -1, "Проведён документ прихода.");
        }
    });

    fLay->addWidget(formGroup);
    fLay->addStretch();

    // ── Right: history ──────────────────────────────────────────────────
    auto *histWidget = new QWidget(page);
    auto *hLay = new QVBoxLayout(histWidget);
    hLay->setContentsMargins(0, 0, 0, 0);
    hLay->setSpacing(8);

    auto *histTitle = new QLabel("История поставок", histWidget);
    histTitle->setObjectName("pageTitle");
    hLay->addWidget(histTitle);

    auto *histView = new QTableView(histWidget);
    histView->setModel(m_incomeHistModel);
    histView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    histView->setAlternatingRowColors(true);
    histView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    histView->verticalHeader()->setVisible(false);
    histView->setSelectionBehavior(QAbstractItemView::SelectRows);
    hLay->addWidget(histView, 1);

    lay->addWidget(formWidget);
    lay->addWidget(histWidget, 1);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Expense
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildExpensePage()
{
    auto *page = new QWidget();
    auto *lay  = new QHBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(24);

    // ── Left: form ──────────────────────────────────────────────────────
    auto *formWidget = new QWidget(page);
    formWidget->setFixedWidth(360);
    auto *fLay = new QVBoxLayout(formWidget);
    fLay->setContentsMargins(0, 0, 0, 0);
    fLay->setSpacing(12);

    auto *titleLbl = new QLabel("Операция расхода", formWidget);
    titleLbl->setObjectName("pageTitle");
    fLay->addWidget(titleLbl);

    auto *formGroup = new QGroupBox("Выдача товара", formWidget);
    auto *form = new QFormLayout(formGroup);
    form->setSpacing(10);
    form->setContentsMargins(16, 12, 16, 16);
    form->setLabelAlignment(Qt::AlignRight);

    m_expProduct = new QComboBox(formGroup);
    m_expQty     = new QSpinBox(formGroup);
    m_expDest    = new QLineEdit(formGroup);
    m_expNote    = new QLineEdit(formGroup);

    m_expQty->setRange(1, 1000000);
    m_expDest->setPlaceholderText("Отдел / покупатель");
    m_expNote->setPlaceholderText("Необязательно");

    form->addRow("Товар:", m_expProduct);
    form->addRow("Количество:", m_expQty);
    form->addRow("Назначение:", m_expDest);
    form->addRow("Примечание:", m_expNote);

    auto *confirmBtn = new QPushButton("✓  Провести расход", formGroup);
    confirmBtn->setObjectName("primaryBtn");
    confirmBtn->setMinimumHeight(40);
    form->addRow("", confirmBtn);

    connect(confirmBtn, &QPushButton::clicked, this, [this]() {
        if (runMovementTransaction(false)) {
            m_expQty->setValue(1);
            m_expDest->clear();
            m_expNote->clear();
            QMessageBox::information(this, "Готово", "Расход зарегистрирован.");
            writeAuditLog("EXPENSE", "expense_orders", -1, "Проведён документ расхода.");
        }
    });

    fLay->addWidget(formGroup);
    fLay->addStretch();

    // ── Right: history ──────────────────────────────────────────────────
    auto *histWidget = new QWidget(page);
    auto *hLay = new QVBoxLayout(histWidget);
    hLay->setContentsMargins(0, 0, 0, 0);
    hLay->setSpacing(8);

    auto *histTitle = new QLabel("История расходов", histWidget);
    histTitle->setObjectName("pageTitle");
    hLay->addWidget(histTitle);

    auto *histView = new QTableView(histWidget);
    histView->setModel(m_expHistModel);
    histView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    histView->setAlternatingRowColors(true);
    histView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    histView->verticalHeader()->setVisible(false);
    histView->setSelectionBehavior(QAbstractItemView::SelectRows);
    hLay->addWidget(histView, 1);

    lay->addWidget(formWidget);
    lay->addWidget(histWidget, 1);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Reports
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildReportsPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Отчёты", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    // Filter buttons row
    auto *filterRow = new QHBoxLayout();
    filterRow->setSpacing(8);

    auto *stockBtn   = new QPushButton("📊  Остатки", page);
    auto *lowBtn     = new QPushButton("⚠️  Низкий запас", page);
    auto *movBtn     = new QPushButton("🔄  Движения", page);
    auto *exportBtn  = new QPushButton("↓  Экспорт CSV", page);

    for (auto *b : {stockBtn, lowBtn, movBtn}) {
        b->setObjectName("filterBtn");
        b->setCheckable(true);
        filterRow->addWidget(b);
    }
    filterRow->addStretch();
    filterRow->addWidget(exportBtn);
    lay->addLayout(filterRow);

    // Filter button group (exclusive)
    auto *filterGroup = new QButtonGroup(page);
    filterGroup->setExclusive(true);
    filterGroup->addButton(stockBtn);
    filterGroup->addButton(lowBtn);
    filterGroup->addButton(movBtn);

    // Report table
    m_reportView = new QTableView(page);
    m_reportView->setModel(m_reportModel);
    m_reportView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_reportView->setAlternatingRowColors(true);
    m_reportView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reportView->verticalHeader()->setVisible(false);
    m_reportView->setSelectionBehavior(QAbstractItemView::SelectRows);
    lay->addWidget(m_reportView, 1);

    // Connections
    connect(stockBtn, &QPushButton::clicked, this, [this]() {
        m_reportModel->setQuery(
            "SELECT p.id AS \"ID\",p.name AS \"Название\","
            "c.name AS \"Категория\",p.unit AS \"Ед.\","
            "p.quantity AS \"Кол-во\",p.min_quantity AS \"Минимум\","
            "p.price AS \"Цена\" "
            "FROM products p LEFT JOIN categories c ON c.id=p.category_id ORDER BY p.name");
        statusBar()->showMessage("Отчёт: текущие остатки");
    });
    connect(lowBtn, &QPushButton::clicked, this, [this]() {
        m_reportModel->setQuery(
            "SELECT p.name AS \"Название\","
            "p.quantity AS \"Остаток\","
            "p.min_quantity AS \"Минимум\","
            "(p.min_quantity-p.quantity) AS \"Дефицит\","
            "p.unit AS \"Ед.\" "
            "FROM products p WHERE p.quantity<p.min_quantity "
            "ORDER BY 4 DESC");
        statusBar()->showMessage("Отчёт: низкий запас");
    });
    connect(movBtn, &QPushButton::clicked, this, [this]() {
        m_reportModel->setQuery(
            "SELECT TO_CHAR(created_at,'DD.MM.YYYY HH24:MI') AS \"Дата\","
            "CASE WHEN kind='INCOME' THEN 'Приход' ELSE 'Расход' END AS \"Тип\","
            "product_name AS \"Товар\","
            "quantity AS \"Кол-во\","
            "details AS \"Источник/Назначение\" "
            "FROM ("
            "  SELECT io.created_at,'INCOME' AS kind,p.name AS product_name,"
            "         ioi.quantity,COALESCE(s.name,'—') AS details "
            "  FROM income_order_items ioi "
            "  JOIN income_orders io ON io.id=ioi.order_id "
            "  JOIN products p ON p.id=ioi.product_id "
            "  LEFT JOIN suppliers s ON s.id=io.supplier_id "
            "  UNION ALL "
            "  SELECT eo.created_at,'EXPENSE',p.name,eoi.quantity,eo.destination "
            "  FROM expense_order_items eoi "
            "  JOIN expense_orders eo ON eo.id=eoi.order_id "
            "  JOIN products p ON p.id=eoi.product_id "
            ") mv ORDER BY created_at DESC LIMIT 500");
        statusBar()->showMessage("Отчёт: журнал движений");
    });

    // CSV export
    connect(exportBtn, &QPushButton::clicked, this, [this]() {
        if (m_reportModel->rowCount() == 0) {
            QMessageBox::information(this, "Экспорт", "Нет данных для экспорта. Сначала выберите отчёт.");
            return;
        }
        const QString path = QFileDialog::getSaveFileName(
            this, "Сохранить отчёт",
            QDir::homePath() + "/отчет.csv",
            "CSV файлы (*.csv)");
        if (path.isEmpty()) return;

        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл.");
            return;
        }
        QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        out.setEncoding(QStringConverter::Utf8);
#else
        out.setCodec("UTF-8");
#endif
        out << QChar(0xFEFF); // UTF-8 BOM for correct Excel decoding
        // Headers
        QStringList headers;
        for (int c = 0; c < m_reportModel->columnCount(); ++c)
            headers << m_reportModel->headerData(c, Qt::Horizontal).toString();
        out << headers.join(";") << "\n";
        // Rows
        for (int r = 0; r < m_reportModel->rowCount(); ++r) {
            QStringList row;
            for (int c = 0; c < m_reportModel->columnCount(); ++c)
                row << m_reportModel->data(m_reportModel->index(r, c)).toString();
            out << row.join(";") << "\n";
        }
        statusBar()->showMessage(QString("Файл сохранён: %1").arg(path));
        QMessageBox::information(this, "Экспорт выполнен",
            QString("Файл успешно сохранён:\n%1").arg(path));
        writeAuditLog("EXPORT", "reports", -1, QString("Экспорт отчёта в CSV: %1").arg(path));
    });

    // Start with stock report
    stockBtn->setChecked(true);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Employees
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildEmployeesPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Сотрудники", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    auto *tableView = new QTableView(page);
    tableView->setModel(m_employeesModel);
    tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tableView->setAlternatingRowColors(true);
    tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView->verticalHeader()->setVisible(false);

    auto *btnRow = new QHBoxLayout();
    auto *addBtn = new QPushButton("+ Добавить", page);
    addBtn->setObjectName("primaryBtn");
    auto *delBtn = new QPushButton("Удалить", page);
    delBtn->setObjectName("dangerBtn");
    auto *refreshBtn = new QPushButton("↻  Обновить", page);

    connect(addBtn, &QPushButton::clicked, this, [this, tableView]() {
        m_employeesModel->insertRow(0);
        writeAuditLog("CREATE", "employees", -1, "Создана новая строка сотрудника (черновик).");
        tableView->scrollToTop();
        tableView->setCurrentIndex(m_employeesModel->index(0, 1));
        tableView->edit(m_employeesModel->index(0, 1));
    });
    connect(delBtn, &QPushButton::clicked, this, [this, tableView]() {
        const auto idx = tableView->currentIndex();
        if (!idx.isValid()) {
            QMessageBox::information(this, "Выбор", "Выберите сотрудника для удаления.");
            return;
        }
        const QString name = m_employeesModel->data(m_employeesModel->index(idx.row(), 1)).toString();
        if (QMessageBox::question(this, "Подтверждение",
                QString("Удалить сотрудника «%1»?").arg(name),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            const int employeeId = m_employeesModel->data(m_employeesModel->index(idx.row(), 0)).toInt();
            m_employeesModel->removeRow(idx.row());
            m_employeesModel->submitAll();
            writeAuditLog("DELETE", "employees", employeeId, QString("Удалён сотрудник: %1").arg(name));
        }
    });
    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        m_employeesModel->select();
        m_employeesModel->setHeaderData(0, Qt::Horizontal, "ID");
        m_employeesModel->setHeaderData(1, Qt::Horizontal, "ФИО");
        m_employeesModel->setHeaderData(2, Qt::Horizontal, "Должность");
        m_employeesModel->setHeaderData(3, Qt::Horizontal, "Логин");
        m_employeesModel->setHeaderData(4, Qt::Horizontal, "Пароль");
        m_employeesModel->setHeaderData(5, Qt::Horizontal, "Роль");
    });

    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addStretch();
    btnRow->addWidget(refreshBtn);

    lay->addWidget(tableView, 1);
    lay->addLayout(btnRow);
    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Audit log
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildAuditPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Журнал операций", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    auto *filterRow = new QHBoxLayout();
    filterRow->setSpacing(8);

    m_auditFromDate = new QDateEdit(QDate::currentDate().addDays(-30), page);
    m_auditFromDate->setCalendarPopup(true);
    m_auditToDate = new QDateEdit(QDate::currentDate(), page);
    m_auditToDate->setCalendarPopup(true);

    m_auditActionFilter = new QComboBox(page);
    m_auditActionFilter->addItems({"Все действия", "CREATE", "UPDATE", "DELETE", "INCOME", "EXPENSE", "EXPORT", "LOGIN"});

    m_auditEntityFilter = new QComboBox(page);
    m_auditEntityFilter->addItems({"Все сущности", "products", "categories", "suppliers",
                                   "income_orders", "expense_orders", "reports"});

    m_auditSearchEdit = new QLineEdit(page);
    m_auditSearchEdit->setPlaceholderText("Поиск по описанию...");
    m_auditSearchEdit->setMinimumWidth(220);

    auto *refreshBtn = new QPushButton("↻  Обновить", page);
    auto *resetBtn = new QPushButton("Сбросить фильтры", page);
    auto *exportBtn = new QPushButton("↓  Экспорт CSV", page);
    exportBtn->setObjectName("primaryBtn");

    filterRow->addWidget(new QLabel("С:", page));
    filterRow->addWidget(m_auditFromDate);
    filterRow->addWidget(new QLabel("По:", page));
    filterRow->addWidget(m_auditToDate);
    filterRow->addWidget(m_auditActionFilter);
    filterRow->addWidget(m_auditEntityFilter);
    filterRow->addWidget(m_auditSearchEdit, 1);
    filterRow->addWidget(refreshBtn);
    filterRow->addWidget(resetBtn);
    filterRow->addWidget(exportBtn);
    lay->addLayout(filterRow);

    m_auditView = new QTableView(page);
    m_auditView->setModel(m_auditModel);
    m_auditView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_auditView->setAlternatingRowColors(true);
    m_auditView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_auditView->verticalHeader()->setVisible(false);
    m_auditView->setSelectionBehavior(QAbstractItemView::SelectRows);
    lay->addWidget(m_auditView, 1);

    connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshAuditLog(); });
    connect(m_auditActionFilter, &QComboBox::currentTextChanged, this, [this]() { refreshAuditLog(); });
    connect(m_auditEntityFilter, &QComboBox::currentTextChanged, this, [this]() { refreshAuditLog(); });
    connect(m_auditFromDate, &QDateEdit::dateChanged, this, [this]() { refreshAuditLog(); });
    connect(m_auditToDate, &QDateEdit::dateChanged, this, [this]() { refreshAuditLog(); });
    connect(m_auditSearchEdit, &QLineEdit::returnPressed, this, [this]() { refreshAuditLog(); });
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        m_auditFromDate->setDate(QDate::currentDate().addDays(-30));
        m_auditToDate->setDate(QDate::currentDate());
        m_auditActionFilter->setCurrentIndex(0);
        m_auditEntityFilter->setCurrentIndex(0);
        m_auditSearchEdit->clear();
        refreshAuditLog();
    });
    connect(exportBtn, &QPushButton::clicked, this, [this]() {
        exportAuditLogCsv();
    });

    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Page: Database schema
// ─────────────────────────────────────────────────────────────────────────────
QWidget* MainWindow::buildSchemaPage()
{
    auto *page = new QWidget();
    auto *lay  = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(16);

    auto *titleLbl = new QLabel("Схема базы данных", page);
    titleLbl->setObjectName("pageTitle");
    lay->addWidget(titleLbl);

    auto *subtitle = new QLabel(
        "Демонстрационная ER-структура приложения: сущности, ключевые поля и связи.",
        page);
    subtitle->setObjectName("sectionTitle");
    subtitle->setWordWrap(true);
    lay->addWidget(subtitle);

    auto *entitiesGroup = new QGroupBox("Сущности", page);
    auto *entitiesLay = new QVBoxLayout(entitiesGroup);
    entitiesLay->setContentsMargins(12, 8, 12, 12);

    auto *entitiesTable = new QTableWidget(8, 3, entitiesGroup);
    entitiesTable->setHorizontalHeaderLabels({"Таблица", "Ключевые поля", "Назначение"});
    entitiesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    entitiesTable->verticalHeader()->setVisible(false);
    entitiesTable->setAlternatingRowColors(true);
    entitiesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    entitiesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    entitiesTable->setFocusPolicy(Qt::NoFocus);

    const QList<QStringList> entitiesRows = {
        {"categories", "id, name, description", "Категории товаров"},
        {"products", "id, name, category_id, unit, quantity", "Карточки товаров и остатки"},
        {"suppliers", "id, name, phone, email, inn", "Контрагенты-поставщики"},
        {"employees", "id, full_name, login, role", "Пользователи системы"},
        {"income_orders", "id, supplier_id, employee_id, created_at", "Шапка документа прихода"},
        {"income_order_items", "id, order_id, product_id, quantity", "Строки документа прихода"},
        {"expense_orders", "id, destination, employee_id, created_at", "Шапка документа расхода"},
        {"expense_order_items", "id, order_id, product_id, quantity", "Строки документа расхода"},
    };

    for (int r = 0; r < entitiesRows.size(); ++r) {
        for (int c = 0; c < entitiesRows[r].size(); ++c)
            entitiesTable->setItem(r, c, new QTableWidgetItem(entitiesRows[r][c]));
    }
    entitiesLay->addWidget(entitiesTable);
    lay->addWidget(entitiesGroup, 1);

    auto *relationsGroup = new QGroupBox("Связи (1:N)", page);
    auto *relationsLay = new QVBoxLayout(relationsGroup);
    relationsLay->setContentsMargins(12, 8, 12, 12);

    auto *relationsTable = new QTableWidget(6, 3, relationsGroup);
    relationsTable->setHorizontalHeaderLabels({"Родитель", "Потомок", "Поле связи"});
    relationsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    relationsTable->verticalHeader()->setVisible(false);
    relationsTable->setAlternatingRowColors(true);
    relationsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    relationsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    relationsTable->setFocusPolicy(Qt::NoFocus);

    const QList<QStringList> relationRows = {
        {"categories", "products", "products.category_id -> categories.id"},
        {"suppliers", "income_orders", "income_orders.supplier_id -> suppliers.id"},
        {"employees", "income_orders", "income_orders.employee_id -> employees.id"},
        {"employees", "expense_orders", "expense_orders.employee_id -> employees.id"},
        {"income_orders + products", "income_order_items", "order_id/product_id -> parent ids"},
        {"expense_orders + products", "expense_order_items", "order_id/product_id -> parent ids"},
    };

    for (int r = 0; r < relationRows.size(); ++r) {
        for (int c = 0; c < relationRows[r].size(); ++c)
            relationsTable->setItem(r, c, new QTableWidgetItem(relationRows[r][c]));
    }
    relationsLay->addWidget(relationsTable);
    lay->addWidget(relationsGroup, 1);

    auto *note = new QLabel(
        "Примечание: структура поддерживает учёт прихода/расхода, отчётность и контроль остатков.",
        page);
    note->setStyleSheet("color:#78716C; font-size:12px; background:transparent;");
    note->setWordWrap(true);
    lay->addWidget(note);

    return page;
}

// ─────────────────────────────────────────────────────────────────────────────
// Navigation
// ─────────────────────────────────────────────────────────────────────────────
void MainWindow::navigateTo(int index)
{
    m_stack->setCurrentIndex(index);
    if (auto *btn = qobject_cast<QPushButton*>(m_navGroup->button(index)))
        btn->setChecked(true);
    if (index == 0) refreshDashboard();
    if (index == 8) refreshAuditLog();
}

void MainWindow::toggleSidebar()
{
    m_sideAnim->stop();
    if (m_sideOpen) {
        m_sideAnim->setStartValue(m_sidebar->maximumWidth());
        m_sideAnim->setEndValue(0);
    } else {
        m_sideAnim->setStartValue(m_sidebar->maximumWidth());
        m_sideAnim->setEndValue(SIDEBAR_W);
    }
    m_sideOpen = !m_sideOpen;
    m_sideAnim->start();
}

// ─────────────────────────────────────────────────────────────────────────────
// Data refresh
// ─────────────────────────────────────────────────────────────────────────────
void MainWindow::refreshAll()
{
    refreshReferenceModels();
    refreshDashboard();
    refreshIncomeHistory();
    refreshExpenseHistory();
    refreshReports();
    refreshAuditLog();
}

void MainWindow::refreshReferenceModels()
{
    m_categoriesModel->select();
    m_categoriesModel->setHeaderData(0, Qt::Horizontal, "ID");
    m_categoriesModel->setHeaderData(1, Qt::Horizontal, "Название");
    m_categoriesModel->setHeaderData(2, Qt::Horizontal, "Описание");

    m_suppliersModel->select();
    m_suppliersModel->setHeaderData(0, Qt::Horizontal, "ID");
    m_suppliersModel->setHeaderData(1, Qt::Horizontal, "Название");
    m_suppliersModel->setHeaderData(2, Qt::Horizontal, "Телефон");
    m_suppliersModel->setHeaderData(3, Qt::Horizontal, "Эл. почта");
    m_suppliersModel->setHeaderData(4, Qt::Horizontal, "Адрес");
    m_suppliersModel->setHeaderData(5, Qt::Horizontal, "ИНН");

    m_productsModel->select();
    m_productsModel->setHeaderData(0, Qt::Horizontal, "ID");
    m_productsModel->setHeaderData(1, Qt::Horizontal, "Название");
    m_productsModel->setHeaderData(2, Qt::Horizontal, "Категория");
    m_productsModel->setHeaderData(3, Qt::Horizontal, "Ед.изм.");
    m_productsModel->setHeaderData(4, Qt::Horizontal, "Мин.остаток");
    m_productsModel->setHeaderData(5, Qt::Horizontal, "Цена, ₽");
    m_productsModel->setHeaderData(6, Qt::Horizontal, "Кол-во");

    m_employeesModel->select();
    m_employeesModel->setHeaderData(0, Qt::Horizontal, "ID");
    m_employeesModel->setHeaderData(1, Qt::Horizontal, "ФИО");
    m_employeesModel->setHeaderData(2, Qt::Horizontal, "Должность");
    m_employeesModel->setHeaderData(3, Qt::Horizontal, "Логин");
    m_employeesModel->setHeaderData(4, Qt::Horizontal, "Пароль");
    m_employeesModel->setHeaderData(5, Qt::Horizontal, "Роль");

    refreshProductCombos();
}

void MainWindow::refreshProductCombos()
{
    m_incomeProduct->clear();
    m_expProduct->clear();
    m_incomeSupplier->clear();
    m_incomeProductIdx.clear();
    m_expProductIdx.clear();
    m_supplierIdx.clear();

    QSqlQuery pq("SELECT id, name FROM products ORDER BY name");
    int i = 0;
    while (pq.next()) {
        const int id     = pq.value(0).toInt();
        const QString nm = pq.value(1).toString();
        m_incomeProduct->addItem(nm);
        m_expProduct->addItem(nm);
        m_incomeProductIdx[i] = id;
        m_expProductIdx[i]    = id;
        ++i;
    }

    QSqlQuery sq("SELECT id, name FROM suppliers ORDER BY name");
    int si = 0;
    while (sq.next()) {
        const int id     = sq.value(0).toInt();
        const QString nm = sq.value(1).toString();
        m_incomeSupplier->addItem(nm);
        m_supplierIdx[si] = id;
        ++si;
    }
}

void MainWindow::refreshDashboard()
{
    QSqlQuery q;
    int lowStockCount = 0;

    q.exec("SELECT COUNT(*) FROM products");
    if (q.next() && m_statProducts)  m_statProducts->setText(q.value(0).toString());

    q.exec("SELECT COUNT(*) FROM products WHERE quantity < min_quantity");
    if (q.next()) {
        lowStockCount = q.value(0).toInt();
        if (m_statLowStock) m_statLowStock->setText(QString::number(lowStockCount));
    }

    q.exec("SELECT COUNT(*) FROM income_orders WHERE created_at::date = CURRENT_DATE");
    if (q.next() && m_statIncomeDay) m_statIncomeDay->setText(q.value(0).toString());

    q.exec("SELECT COUNT(*) FROM expense_orders WHERE created_at::date = CURRENT_DATE");
    if (q.next() && m_statExpDay)    m_statExpDay->setText(q.value(0).toString());

    m_dashMovModel->setQuery(QString::fromUtf8(SQL_MOVEMENTS));
    m_dashAlertModel->setQuery(QString::fromUtf8(SQL_LOW_STOCK));

    if (lowStockCount > 0 && lowStockCount != m_lastLowStockCount)
        showLowStockNotification(lowStockCount);
    m_lastLowStockCount = lowStockCount;
}

void MainWindow::showLowStockNotification(int lowStockCount)
{
    if (!m_lowStockToast) {
        m_lowStockToast = new QLabel(this);
        m_lowStockToast->setObjectName("lowStockToast");
        m_lowStockToast->setWordWrap(true);
        m_lowStockToast->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_lowStockToast->setStyleSheet(
            "QLabel#lowStockToast {"
            "background-color:#2A0F0F;"
            "color:#FCA5A5;"
            "border:1px solid #991B1B;"
            "border-radius:10px;"
            "padding:10px 12px;"
            "font-size:12px;"
            "font-weight:600;"
            "}");
        m_lowStockToast->setFixedWidth(340);
        m_lowStockToast->setMinimumHeight(72);
        m_lowStockToast->hide();

        m_toastOpacity = new QGraphicsOpacityEffect(m_lowStockToast);
        m_toastOpacity->setOpacity(0.0);
        m_lowStockToast->setGraphicsEffect(m_toastOpacity);

        m_toastFadeAnim = new QPropertyAnimation(m_toastOpacity, "opacity", this);
        m_toastFadeAnim->setDuration(260);
    }

    QStringList samples;
    const int previewCount = qMin(3, m_dashAlertModel->rowCount());
    for (int i = 0; i < previewCount; ++i)
        samples << m_dashAlertModel->data(m_dashAlertModel->index(i, 0)).toString();

    QString msg = QString("⚠ Низкий остаток: %1 поз.").arg(lowStockCount);
    if (!samples.isEmpty())
        msg += "\n" + samples.join(", ");
    m_lowStockToast->setText(msg);

    const int margin = 18;
    const int x = width() - m_lowStockToast->width() - margin;
    const int y = 72;
    m_lowStockToast->move(qMax(margin, x), y);
    m_lowStockToast->raise();
    m_lowStockToast->show();

    m_toastFadeAnim->stop();
    m_toastFadeAnim->setStartValue(0.0);
    m_toastFadeAnim->setEndValue(1.0);
    m_toastFadeAnim->start();

    QTimer::singleShot(4200, this, [this]() {
        if (!m_lowStockToast || !m_lowStockToast->isVisible())
            return;
        m_toastFadeAnim->stop();
        m_toastFadeAnim->setStartValue(m_toastOpacity->opacity());
        m_toastFadeAnim->setEndValue(0.0);
        m_toastFadeAnim->start();
        QTimer::singleShot(300, this, [this]() {
            if (m_toastOpacity && m_toastOpacity->opacity() <= 0.01 && m_lowStockToast)
                m_lowStockToast->hide();
        });
    });
}

void MainWindow::refreshIncomeHistory()
{
    m_incomeHistModel->setQuery(QString::fromUtf8(SQL_INCOME_HIST));
}

void MainWindow::refreshExpenseHistory()
{
    m_expHistModel->setQuery(QString::fromUtf8(SQL_EXPENSE_HIST));
}

void MainWindow::refreshReports()
{
    m_reportModel->setQuery(
        "SELECT p.id AS \"ID\",p.name AS \"Название\","
        "c.name AS \"Категория\","
        "p.quantity AS \"Кол-во\","
        "p.min_quantity AS \"Минимум\","
        "p.price AS \"Цена\" "
        "FROM products p LEFT JOIN categories c ON c.id=p.category_id ORDER BY p.name");
}

void MainWindow::refreshAuditLog()
{
    if (!m_auditModel) return;

    QString sql =
        "SELECT TO_CHAR(created_at,'DD.MM.YYYY HH24:MI') AS \"Дата/время\","
        "actor AS \"Пользователь\","
        "action AS \"Действие\","
        "entity AS \"Сущность\","
        "COALESCE(entity_id::text,'—') AS \"ID\","
        "details AS \"Описание\" "
        "FROM audit_log "
        "WHERE created_at::date BETWEEN :from_date AND :to_date ";

    const QString action = m_auditActionFilter ? m_auditActionFilter->currentText() : QString("Все действия");
    const QString entity = m_auditEntityFilter ? m_auditEntityFilter->currentText() : QString("Все сущности");
    const QString search = m_auditSearchEdit ? m_auditSearchEdit->text().trimmed() : QString();
    const QDate fromDate = m_auditFromDate ? m_auditFromDate->date() : QDate::currentDate().addDays(-30);
    const QDate toDate = m_auditToDate ? m_auditToDate->date() : QDate::currentDate();

    if (action != "Все действия")
        sql += "AND action = :action ";
    if (entity != "Все сущности")
        sql += "AND entity = :entity ";
    if (!search.isEmpty())
        sql += "AND details ILIKE :search ";

    sql += "ORDER BY created_at DESC LIMIT 500";

    QSqlQuery query(QSqlDatabase::database());
    query.prepare(sql);
    query.bindValue(":from_date", fromDate);
    query.bindValue(":to_date", toDate);
    if (action != "Все действия")
        query.bindValue(":action", action);
    if (entity != "Все сущности")
        query.bindValue(":entity", entity);
    if (!search.isEmpty())
        query.bindValue(":search", QString("%%%1%%").arg(search));

    if (!query.exec()) {
        statusBar()->showMessage("Журнал операций: ошибка загрузки.");
        return;
    }

    m_auditModel->setQuery(std::move(query));
    if (m_auditModel->lastError().isValid()) {
        statusBar()->showMessage("Журнал операций: ошибка модели.");
    } else if (m_auditModel->rowCount() == 0) {
        statusBar()->showMessage("Журнал операций: записи не найдены.");
    }
}

bool MainWindow::exportAuditLogCsv()
{
    if (!m_auditModel || m_auditModel->rowCount() == 0) {
        QMessageBox::information(this, "Экспорт", "Нет данных для экспорта.");
        return false;
    }

    const QString path = QFileDialog::getSaveFileName(
        this, "Сохранить журнал операций",
        QDir::homePath() + "/audit_log.csv",
        "CSV файлы (*.csv)");
    if (path.isEmpty()) return false;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл.");
        return false;
    }

    QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    out.setEncoding(QStringConverter::Utf8);
#else
    out.setCodec("UTF-8");
#endif
    out << QChar(0xFEFF);

    QStringList headers;
    for (int c = 0; c < m_auditModel->columnCount(); ++c)
        headers << m_auditModel->headerData(c, Qt::Horizontal).toString();
    out << headers.join(";") << "\n";

    for (int r = 0; r < m_auditModel->rowCount(); ++r) {
        QStringList row;
        for (int c = 0; c < m_auditModel->columnCount(); ++c)
            row << m_auditModel->data(m_auditModel->index(r, c)).toString();
        out << row.join(";") << "\n";
    }

    statusBar()->showMessage(QString("Журнал операций экспортирован: %1").arg(path));
    writeAuditLog("EXPORT", "reports", -1, "Экспорт журнала операций в CSV");
    return true;
}

bool MainWindow::writeAuditLog(const QString &action, const QString &entity, int entityId,
                               const QString &details, const QString &actor)
{
    QSqlQuery query(QSqlDatabase::database());
    query.prepare("INSERT INTO audit_log(actor, action, entity, entity_id, details) "
                  "VALUES(:actor, :action, :entity, :entity_id, :details)");
    query.bindValue(":actor", actor);
    query.bindValue(":action", action);
    query.bindValue(":entity", entity);
    if (entityId >= 0)
        query.bindValue(":entity_id", entityId);
    else
        query.bindValue(":entity_id", QVariant());
    query.bindValue(":details", details);

    if (!query.exec()) {
        statusBar()->showMessage("Внимание: не удалось записать операцию в журнал.");
        return false;
    }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Transaction: income / expense
// ─────────────────────────────────────────────────────────────────────────────
bool MainWindow::runMovementTransaction(bool isIncome)
{
    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::critical(this, "Ошибка", "Не удалось начать транзакцию.");
        return false;
    }

    QSqlQuery query(db);
    bool ok = false;

    if (isIncome) {
        const int    productId  = m_incomeProductIdx.value(m_incomeProduct->currentIndex(), -1);
        const int    supplierId = m_supplierIdx.value(m_incomeSupplier->currentIndex(), -1);
        const int    qty        = m_incomeQty->value();
        const double price      = m_incomePrice->value();
        const QString note      = m_incomeNote->text();

        if (productId < 0 || supplierId < 0) {
            QMessageBox::warning(this, "Валидация",
                "Сначала создайте товар и поставщика.");
            db.rollback();
            return false;
        }

        query.prepare("INSERT INTO income_orders(supplier_id,note) VALUES(:s,:n) RETURNING id");
        query.bindValue(":s", supplierId);
        query.bindValue(":n", note);
        if (!query.exec() || !query.next()) {
            db.rollback();
            QMessageBox::critical(this, "Ошибка", query.lastError().text());
            return false;
        }
        const int orderId = query.value(0).toInt();

        query.prepare("INSERT INTO income_order_items(order_id,product_id,quantity,unit_price) "
                      "VALUES(:o,:p,:q,:pr)");
        query.bindValue(":o",  orderId);
        query.bindValue(":p",  productId);
        query.bindValue(":q",  qty);
        query.bindValue(":pr", price);
        if (!query.exec()) {
            db.rollback();
            QMessageBox::critical(this, "Ошибка", query.lastError().text());
            return false;
        }

        query.prepare("UPDATE products SET quantity=quantity+:q, price=:pr WHERE id=:id");
        query.bindValue(":q",  qty);
        query.bindValue(":pr", price);
        query.bindValue(":id", productId);
        ok = query.exec();

    } else {
        const int    productId  = m_expProductIdx.value(m_expProduct->currentIndex(), -1);
        const int    qty        = m_expQty->value();
        const QString dest      = m_expDest->text().trimmed();
        const QString note      = m_expNote->text();

        if (productId < 0 || dest.isEmpty()) {
            QMessageBox::warning(this, "Валидация",
                "Заполните поля «Товар» и «Назначение».");
            db.rollback();
            return false;
        }

        query.prepare("SELECT quantity FROM products WHERE id=:id");
        query.bindValue(":id", productId);
        if (!query.exec() || !query.next()) {
            db.rollback();
            QMessageBox::critical(this, "Ошибка", "Не удалось прочитать остаток.");
            return false;
        }
        if (query.value(0).toInt() < qty) {
            db.rollback();
            QMessageBox::warning(this, "Недостаток товара",
                QString("На складе только %1 шт., запрошено %2 шт.")
                    .arg(query.value(0).toInt()).arg(qty));
            return false;
        }

        query.prepare("INSERT INTO expense_orders(destination,note) VALUES(:d,:n) RETURNING id");
        query.bindValue(":d", dest);
        query.bindValue(":n", note);
        if (!query.exec() || !query.next()) {
            db.rollback();
            QMessageBox::critical(this, "Ошибка", query.lastError().text());
            return false;
        }
        const int orderId = query.value(0).toInt();

        query.prepare("INSERT INTO expense_order_items(order_id,product_id,quantity) "
                      "VALUES(:o,:p,:q)");
        query.bindValue(":o", orderId);
        query.bindValue(":p", productId);
        query.bindValue(":q", qty);
        if (!query.exec()) {
            db.rollback();
            QMessageBox::critical(this, "Ошибка", query.lastError().text());
            return false;
        }

        query.prepare("UPDATE products SET quantity=quantity-:q WHERE id=:id");
        query.bindValue(":q",  qty);
        query.bindValue(":id", productId);
        ok = query.exec();
    }

    if (!ok) {
        db.rollback();
        QMessageBox::critical(this, "Ошибка", query.lastError().text());
        return false;
    }
    if (!db.commit()) {
        db.rollback();
        QMessageBox::critical(this, "Ошибка", "Ошибка подтверждения транзакции.");
        return false;
    }

    refreshReferenceModels();
    refreshDashboard();
    refreshIncomeHistory();
    refreshExpenseHistory();
    return true;
}
